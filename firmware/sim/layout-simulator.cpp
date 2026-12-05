// The host views' layouts in the Arcade: the files the firmware carries, a text read in place of one
// so the Screens tab shows an edited file at once, the places of the widgets the scene shows, the
// JSON Schema the editor completes and checks a file with, and the C++ reference of the notices for
// the pixel comparison.
#include <emscripten/bind.h>
#include <string>
#include <vector>
#include "components/slide-reader.h"
#include "host/views/host-layouts.h"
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
    case Value::FILES:
        return "{\"type\": \"array\", \"items\": {\"type\": \"string\"}" + about + "}";
    case Value::WIDGETS:
        return "{\"$ref\": \"#/$defs/widgets\"" + about + "}";
    case Value::ANIMATION:
        return "{\"$ref\": \"#/$defs/animation\"" + about + "}";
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
    for (size_t i = 0; i < HostLayouts::count(); ++i) {
        out.call<void>("push", std::string(HostLayouts::name(i)));
    }
    return out;
}

// Gets the text of a layout the firmware carries, "" for a name it carries no file of.
std::string layoutText(std::string name) {
    for (size_t i = 0; i < HostLayouts::count(); ++i) {
        if (name == HostLayouts::name(i)) {
            size_t bytes = 0;
            const char* text = HostLayouts::text(i, bytes);
            return std::string(text, bytes);
        }
    }
    return "";
}

// Reads a text in place of a layout the firmware carries, until the next call. Returns {ok,
// problems}, each problem {file, line, column, text}. The view takes it at its next build.
val layoutLoad(std::string name, std::string yaml) {
    Collected collected;
    const bool ok = HostLayouts::replace(name.c_str(), yaml.data(), yaml.size(), collected);
    val out = val::object();
    out.set("ok", ok);
    out.set("problems", collected.problems);
    return out;
}

// Gets the places of the widgets of the notice the scene shown built from its layout file, each
// {index, x, y, width, height} in the screen's pixels, by the widget's place in the layout's order.
// A widget the notice left out has none. The list is empty where the scene shows no such notice.
val layoutBoxes() {
    val out = val::array();
    const Slide* slide = galleryBuilt();
    if (slide == nullptr) {
        return out;
    }
    lv_obj_update_layout(lv_screen_active());
    for (uint16_t i = 0; i < Slide::WIDGETS; ++i) {
        lv_obj_t* o = slide->object(i);
        if (o == nullptr) {
            continue;
        }
        lv_area_t a;
        lv_obj_get_coords(o, &a);
        val box = val::object();
        box.set("index", i);
        box.set("x", a.x1);
        box.set("y", a.y1);
        box.set("width", lv_area_get_width(&a));
        box.set("height", lv_area_get_height(&a));
        out.call<void>("push", box);
    }
    return out;
}

// Gets the JSON Schema of a host's layout, or of a game's slide where host is false, from the
// slide reader's tables.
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
    std::string oneOf;
    std::string defs;
    bool firstKind = true;
    for (size_t k = 0; k < kindCount; ++k) {
        const SlideReader::Kind& kind = kinds[k];
        if (kind.host && !host) {
            continue;
        }
        kindNames += (firstKind ? "" : ", ") + quoted(kind.name);
        oneOf += std::string(firstKind ? "" : ", ") + "{\"$ref\": \"#/$defs/kind_" + kind.name +
                 "\"}";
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
           kindNames + "]}}, \"oneOf\": [" + oneOf +
           "]}, "
           "\"color\": {\"enum\": [" +
           names(SlideReader::colorName) +
           "]}, "
           "\"font\": {\"enum\": [" +
           names(SlideReader::fontName) +
           "]}, "
           "\"animation\": {\"type\": \"object\", \"additionalProperties\": false, "
           "\"required\": [\"property\", \"ms\"], \"properties\": {" +
           animationProperties + "}}" + defs + "}}";
}

}   // namespace

EMSCRIPTEN_BINDINGS(layouts) {
    emscripten::function("layoutNames", &layoutNames);
    emscripten::function("layoutText", &layoutText);
    emscripten::function("layoutLoad", &layoutLoad);
    emscripten::function("layoutSchema", &layoutSchema);
    emscripten::function("layoutBoxes", &layoutBoxes);
    emscripten::function("screenReference", &galleryReference);
}
