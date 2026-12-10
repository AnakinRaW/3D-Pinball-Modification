// The host views' layouts in the Arcade: the files the firmware carries, a text read in place of
// one so the Screens tab shows an edited file at once, the places of the widgets the scene shows,
// the JSON Schema the editor completes and checks a file with.
#include <emscripten/bind.h>
#include <string>
#include <vector>
#include <stdio.h>
#include <string.h>
#include "components/slide-reader.h"
#include "game/game.h"
#include "game/players-strip.h"
#include "host/views/view-files.h"
#include "view-gallery.h"

using emscripten::val;

namespace {

/// Collects the mistakes of a layout for the browser.
class Collected : public FileReport {
public:
    void found(const FileProblem& p) override {
        val o = val::object();
        o.set("file", std::string(p.file));
        o.set("line", p.line);
        o.set("column", p.column);
        o.set("text", std::string(p.text));
        problems.call<void>("push", o);
    }

    val problems = val::array();
};

/// Writes a text as a JSON string.
std::string quoted(const char* s) {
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

/// Writes the schema of one key's value.
std::string valueSchema(const SlideReader::Key& key) {
    using Value = SlideReader::Value;
    const std::string about = ", \"description\": " + quoted(key.about);
    switch (key.value) {
    case Value::NUMBER:
        return "{\"type\": \"integer\", \"minimum\": " + std::to_string(key.min) +
               ", \"maximum\": " + std::to_string(key.max) + about + "}";
    case Value::SIZE:
        return "{\"anyOf\": [{\"type\": \"integer\", \"minimum\": " + std::to_string(key.min) +
               ", \"maximum\": " + std::to_string(key.max) +
               "}, {\"type\": \"string\", \"pattern\": \"^(100|[1-9]?[0-9])%$\"}, "
               "{\"const\": \"content\"}]" +
               about + "}";
    case Value::TEXT:
        return "{\"type\": \"string\"" + about + "}";
    case Value::CHOICE: {
        std::string out = "{\"enum\": [";
        for (uint8_t i = 0; i < key.choiceCount; ++i) {
            out += (i > 0 ? ", " : "") + quoted(key.choices[i]);
        }
        return out + "]" + about + "}";
    }
    case Value::FLAG:
        return "{\"type\": \"boolean\"" + about + "}";
    case Value::COLOR:
        return "{\"$ref\": \"#/$defs/color\"" + about + "}";
    case Value::FONT:
        return "{\"$ref\": \"#/$defs/font\"" + about + "}";
    case Value::FONT_SIZE:
        return "{\"$ref\": \"#/$defs/size\"" + about + "}";
    case Value::SPACING: {
        const std::string side = "{\"type\": \"integer\", \"minimum\": " + std::to_string(key.min) +
                                 ", \"maximum\": " + std::to_string(key.max) + "}";
        return "{\"anyOf\": [" + side + ", {\"type\": \"array\", \"items\": " + side +
               ", \"minItems\": 2, \"maxItems\": 4, \"not\": {\"minItems\": 3, "
               "\"maxItems\": 3}}]" +
               about + "}";
    }
    case Value::FILES:
        return "{\"type\": \"array\", \"items\": {\"type\": \"string\"}" + about + "}";
    case Value::WIDGETS:
        return "{\"$ref\": \"#/$defs/widgets\"" + about + "}";
    case Value::ANIMATION:
        return "{\"$ref\": \"#/$defs/animation\"" + about + "}";
    case Value::TRANSITIONS:
        // A name holds one animation or a list of them.
        return "{\"type\": \"object\", \"additionalProperties\": {\"anyOf\": [{\"$ref\": "
               "\"#/$defs/animation\"}, {\"type\": \"array\", \"items\": {\"$ref\": "
               "\"#/$defs/animation\"}, \"minItems\": 1}]}" +
               about + "}";
    case Value::STATES: {
        // A state holds keys of the widget's kind, which the reader checks.
        std::string states;
        for (size_t i = 0; SlideReader::stateName(i) != nullptr; ++i) {
            states += (i > 0 ? ", " : "") + quoted(SlideReader::stateName(i));
        }
        return "{\"type\": \"object\", \"propertyNames\": {\"enum\": [" + states +
               "]}, \"additionalProperties\": {\"type\": \"object\"}" + about + "}";
    }
    case Value::TEMPLATE:
        return "{\"type\": \"string\"" + about + "}";
    }
    return "{}";
}

/// Writes the properties of a list of keys, each after a comma but the first.
std::string properties(const SlideReader::Key* const* keys, size_t count, bool host, bool& first) {
    std::string out;
    for (size_t i = 0; i < count; ++i) {
        if (keys[i]->host && !host) {
            continue;
        }
        out += (first ? "" : ", ") + quoted(keys[i]->name) + ": " + valueSchema(*keys[i]);
        first = false;
    }
    return out;
}

/// Writes a list of names from a function that gives nullptr past the last.
std::string names(const char* (*name)(size_t)) {
    std::string out;
    for (size_t i = 0; name(i) != nullptr; ++i) {
        out += (i > 0 ? ", " : "") + quoted(name(i));
    }
    return out;
}

// Gets the names of the layouts the firmware carries.
val layoutNames() {
    val out = val::array();
    for (size_t i = 0; i < viewFiles().count(); ++i) {
        out.call<void>("push", std::string(viewFiles().name(i)));
    }
    return out;
}

// Gets the text of a layout the firmware carries, "" for a name it carries no file of.
std::string layoutText(std::string name) {
    for (size_t i = 0; i < viewFiles().count(); ++i) {
        if (name == viewFiles().name(i)) {
            size_t bytes = 0;
            const char* text = viewFiles().text(i, bytes);
            return std::string(text, bytes);
        }
    }
    return "";
}

// Gets the names of the values a layout shows in braces, such as "score" for "{score}". A game's
// slide, named "<id>/<slide>", takes the values its game names, and so does a game's template. A
// template of the firmware takes those of a strip of players. A host's view takes none, since its
// class fills the texts.
val layoutValues(std::string name) {
    val out = val::array();
    const size_t slash = name.find('/');
    if (slash == std::string::npos) {
        return out;
    }
    if (name.compare(0, slash, "templates") == 0) {
        for (const char* v : PlayersStrip::VALUES) {
            out.call<void>("push", std::string(v));
        }
        return out;
    }
    const std::string id = name.substr(0, slash);
    for (size_t i = 0; i < GAME_COUNT; ++i) {
        if (id != GAMES[i]->id()) {
            continue;
        }
        size_t count = 0;
        const char* const* values = GAMES[i]->slideValues(count);
        for (size_t v = 0; v < count; ++v) {
            out.call<void>("push", std::string(values[v]));
        }
    }
    return out;
}

// Reads a text in place of a layout the firmware carries, until the next call. Returns {ok,
// problems}, each problem {file, line, column, text}. The view takes it at its next build.
val layoutLoad(std::string name, std::string yaml) {
    Collected collected;
    const bool ok = viewFiles().replace(name.c_str(), yaml.data(), yaml.size(), collected);
    val out = val::object();
    out.set("ok", ok);
    out.set("problems", collected.problems);
    return out;
}

// Gets the places of the widgets of the view the scene shown built from a layout file, each
// {index, x, y, width, height} in the screen's pixels, with index the widget's place in the
// layout's order. A widget the view left out has none. A widget built for each item of a list gives
// a place for every item, in the order of the items. The list is empty where the scene shows no
// view of that file.
val layoutBoxes(std::string name) {
    val out = val::array();
    size_t count = 0;
    const GalleryObject* objects = galleryObjects(name.c_str(), count);
    lv_obj_update_layout(lv_screen_active());
    for (size_t k = 0; k < count; ++k) {
        lv_area_t a;
        lv_obj_get_coords(objects[k].object, &a);
        val box = val::object();
        box.set("index", objects[k].index);
        box.set("x", a.x1);
        box.set("y", a.y1);
        box.set("width", lv_area_get_width(&a));
        box.set("height", lv_area_get_height(&a));
        out.call<void>("push", box);
    }
    return out;
}

// Gets the names of the transitions a layout holds, each once, in the order of its file.
val layoutTransitions(std::string name) {
    val out = val::array();
    const SlideLayout* layout = viewFiles().find(name.c_str());
    for (uint8_t t = 0; layout != nullptr && t < layout->transitionTotal(); ++t) {
        const char* n = layout->transition(t).name;
        bool seen = false;
        for (uint8_t e = 0; e < t; ++e) {
            seen = seen || strcmp(layout->transition(e).name, n) == 0;
        }
        if (!seen) {
            out.call<void>("push", std::string(n));
        }
    }
    return out;
}

// Plays a transition on the view of a layout file the scene shows. Returns false where it shows
// none.
bool layoutPlay(std::string name, std::string transition) {
    return galleryPlay(name.c_str(), transition.c_str());
}

// Gets the JSON Schema of a host's layout, or of a game's slide where host is false, from the
// slide reader's tables.
// Gets the palette's colors by their names, each as "#rrggbb", for the editor's swatches.
val layoutColors() {
    val out = val::object();
    for (size_t i = 0; SlideReader::colorName(i) != nullptr; ++i) {
        char hex[sizeof "#rrggbb"];
        snprintf(hex, sizeof hex, "#%06lx", static_cast<unsigned long>(SlideReader::colorRgb(i)));
        out.set(SlideReader::colorName(i), std::string(hex));
    }
    return out;
}

std::string layoutSchema(bool host) {
    size_t kindCount = 0;
    size_t commonCount = 0;
    size_t animationCount = 0;
    const SlideReader::Kind* kinds = SlideReader::kinds(kindCount);
    const SlideReader::Key* common = SlideReader::commonKeys(commonCount);
    const SlideReader::Key* animation = SlideReader::animationKeys(animationCount);
    std::vector<const SlideReader::Key*> commonKeys;
    for (size_t i = 0; i < commonCount; ++i) {
        commonKeys.push_back(&common[i]);
    }
    std::vector<const SlideReader::Key*> animationKeys;
    for (size_t i = 0; i < animationCount; ++i) {
        animationKeys.push_back(&animation[i]);
    }
    std::string kindNames;
    // A widget's type picks the keys of its kind. Each kind is checked only where the type names
    // it, so a file checks in one pass through its widgets, however deep they lie.
    std::string kindChecks;
    std::string defs;
    bool firstKind = true;
    for (size_t k = 0; k < kindCount; ++k) {
        const SlideReader::Kind& kind = kinds[k];
        if (kind.host && !host) {
            continue;
        }
        kindNames += (firstKind ? "" : ", ") + quoted(kind.name);
        kindChecks += std::string(firstKind ? "" : ", ") +
                      "{\"if\": {\"properties\": {\"type\": {\"const\": " + quoted(kind.name) +
                      "}}}, \"then\": {\"$ref\": \"#/$defs/kind_" + kind.name + "\"}}";
        firstKind = false;
        bool first = false;
        defs += std::string(", \"kind_") + kind.name +
                "\": {\"type\": \"object\", \"description\": " + quoted(kind.about) +
                ", \"required\": [\"type\"], \"additionalProperties\": false, \"properties\": "
                "{\"type\": {\"const\": " +
                quoted(kind.name) + "}" +
                properties(commonKeys.data(), commonKeys.size(), host, first) +
                properties(kind.keys, kind.keyCount, host, first) + "}}";
    }
    // A font's sizes are those it comes in. A widget without a font takes the standard font's.
    std::string allSizes;
    std::vector<uint8_t> seen;
    for (size_t f = 0; SlideReader::fontName(f) != nullptr; ++f) {
        std::string sizes;
        for (size_t i = 0; SlideReader::fontSize(f, i) != 0; ++i) {
            const uint8_t px = SlideReader::fontSize(f, i);
            sizes += (i > 0 ? ", " : "") + std::to_string(px);
            bool known = false;
            for (uint8_t p : seen) {
                known = known || p == px;
            }
            if (!known) {
                seen.push_back(px);
                allSizes += (allSizes.empty() ? "" : ", ") + std::to_string(px);
            }
        }
        const std::string when =
            f == SlideReader::standardFont()
                ? "{\"not\": {\"required\": [\"font\"]}}"
                : "{\"required\": [\"font\"], \"properties\": {\"font\": {\"const\": " +
                      quoted(SlideReader::fontName(f)) + "}}}";
        kindChecks += ", {\"if\": " + when +
                      ", \"then\": {\"properties\": {\"size\": {\"enum\": [" + sizes + "]}}}}";
        if (f == SlideReader::standardFont()) {
            kindChecks += ", {\"if\": {\"required\": [\"font\"], \"properties\": "
                          "{\"font\": {\"const\": " +
                          quoted(SlideReader::fontName(f)) +
                          "}}}, \"then\": {\"properties\": {\"size\": {\"enum\": [" + sizes +
                          "]}}}}";
        }
    }
    bool firstAnimation = true;
    const std::string animationProperties =
        properties(animationKeys.data(), animationKeys.size(), host, firstAnimation);
    return "{\"$schema\": \"https://json-schema.org/draft/2020-12/schema\", "
           "\"type\": \"object\", \"additionalProperties\": false, \"required\": [\"widgets\"], "
           "\"properties\": {\"widgets\": {\"$ref\": \"#/$defs/widgets\"}}, "
           "\"$defs\": {"
           "\"widgets\": {\"type\": \"array\", \"items\": {\"$ref\": \"#/$defs/widget\"}}, "
           "\"widget\": {\"type\": \"object\", \"required\": [\"type\"], \"properties\": "
           "{\"type\": {\"enum\": [" +
           kindNames + "]}}, \"allOf\": [" + kindChecks +
           "]}, "
           "\"color\": {\"enum\": [" +
           names(SlideReader::colorName) +
           "]}, "
           "\"font\": {\"enum\": [" +
           names(SlideReader::fontName) +
           "]}, "
           "\"size\": {\"enum\": [" +
           allSizes +
           "]}, "
           "\"animation\": {\"type\": \"object\", \"additionalProperties\": false, "
           "\"required\": [\"property\", \"ms\"], \"properties\": {" +
           animationProperties + "}}" + defs + "}}";
}

}   // namespace

EMSCRIPTEN_BINDINGS(layouts) {
    emscripten::function("layoutNames", &layoutNames);
    emscripten::function("layoutText", &layoutText);
    emscripten::function("layoutValues", &layoutValues);
    emscripten::function("layoutLoad", &layoutLoad);
    emscripten::function("layoutSchema", &layoutSchema);
    emscripten::function("layoutColors", &layoutColors);
    emscripten::function("layoutBoxes", &layoutBoxes);
    emscripten::function("layoutTransitions", &layoutTransitions);
    emscripten::function("layoutPlay", &layoutPlay);
}
