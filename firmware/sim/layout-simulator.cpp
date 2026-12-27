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

/// Gets a reference to a definition, such as "widgets".
val ref(const std::string& name) {
    return with("$ref", text(("#/$defs/" + name).c_str()));
}

/// Gets the schema of a whole number from @p min to @p max.
val number(int32_t min, int32_t max) {
    val o = typed("integer");
    o.set("minimum", min);
    o.set("maximum", max);
    return o;
}

/// Gets the schema of one key's value without its description.
val bare(const SlideReader::Key& key) {
    using Value = SlideReader::Value;
    switch (key.value) {
    case Value::NUMBER:
        return number(key.min, key.max);
    case Value::SIZE: {
        val percent = typed("string");
        percent.set("pattern", text("^(100|[1-9]?[0-9])%$"));
        return with("anyOf",
                    list({number(key.min, key.max), percent, with("const", text("content"))}));
    }
    case Value::TEXT:
    case Value::TEMPLATE:
        return typed("string");
    case Value::CHOICE: {
        val choices = val::array();
        for (uint8_t i = 0; i < key.choiceCount; ++i) {
            choices.call<void>("push", text(key.choices[i]));
        }
        return with("enum", choices);
    }
    case Value::FLAG:
        return typed("boolean");
    case Value::COLOR:
        return ref("color");
    case Value::FONT:
        return ref("font");
    case Value::FONT_SIZE:
        return ref("size");
    case Value::SPACING: {
        // Two or four sides, never three.
        val sides = typed("array");
        sides.set("items", number(key.min, key.max));
        sides.set("minItems", 2);
        sides.set("maxItems", 4);
        val three = val::object();
        three.set("minItems", 3);
        three.set("maxItems", 3);
        sides.set("not", three);
        return with("anyOf", list({number(key.min, key.max), sides}));
    }
    case Value::FILES: {
        val o = typed("array");
        o.set("items", typed("string"));
        return o;
    }
    case Value::CHILDREN:
        return ref("widgets");
    case Value::ANIMATION:
        return ref("animation");
    case Value::TRANSITIONS: {
        // A name holds one animation or a list of them.
        val animations = typed("array");
        animations.set("items", ref("animation"));
        animations.set("minItems", 1);
        val o = typed("object");
        o.set("additionalProperties", with("anyOf", list({ref("animation"), animations})));
        return o;
    }
    case Value::STATES: {
        // A state holds keys of the widget's kind, which the reader checks.
        val states = val::array();
        for (size_t i = 0; SlideReader::stateName(i) != nullptr; ++i) {
            states.call<void>("push", text(SlideReader::stateName(i)));
        }
        val o = typed("object");
        o.set("propertyNames", with("enum", states));
        o.set("additionalProperties", typed("object"));
        return o;
    }
    }
    return val::object();
}

/// Gets the schema of one key's value with its description.
val valueSchema(const SlideReader::Key& key) {
    val out = bare(key);
    out.set("description", text(key.about));
    return out;
}

/// Adds the schemas of a list of keys to @p out, leaving out a host's key unless @p host is set.
void properties(val& out, const SlideReader::Key* const* keys, size_t count, bool host) {
    for (size_t i = 0; i < count; ++i) {
        if (keys[i]->host && !host) {
            continue;
        }
        out.set(keys[i]->name, valueSchema(*keys[i]));
    }
}

/// Gets a list of names from a function that gives nullptr past the last.
val names(const char* (*name)(size_t)) {
    val out = val::array();
    for (size_t i = 0; name(i) != nullptr; ++i) {
        out.call<void>("push", text(name(i)));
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

// Gets the JSON Schema of a file from the slide reader's tables. The format is "host" for a host's
// layout, "slide" for a game's slide and "template" for a template.
val layoutSchema(std::string format) {
    const bool host = format == "host";
    const bool templated = format == "template";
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
    val defs = val::object();
    // A widget is an object of one property, named after its kind, which holds the kind's keys or
    // nothing.
    val kindRefs = val::object();
    for (size_t k = 0; k < kindCount; ++k) {
        const SlideReader::Kind& kind = kinds[k];
        if (kind.host && !host) {
            continue;
        }
        const std::string def = std::string("kind_") + kind.name;
        kindRefs.set(kind.name, ref(def));
        val properties = val::object();
        ::properties(properties, commonKeys.data(), commonKeys.size(), host);
        ::properties(properties, kind.keys, kind.keyCount, host);
        val schema = val::object();
        schema.set("type", list({text("object"), text("null")}));
        schema.set("description", text(kind.about));
        schema.set("additionalProperties", false);
        schema.set("properties", properties);
        schema.set("allOf", list({ref("font_sizes")}));
        defs.set(def.c_str(), schema);
    }
    // A font's sizes are checked inside each kind, so a file checks in one pass through its
    // widgets, however deep they lie.
    val kindChecks = val::array();
    // A font's sizes are those it comes in. A widget without a font takes the standard font's.
    val allSizes = val::array();
    std::vector<uint8_t> seen;
    for (size_t f = 0; SlideReader::fontName(f) != nullptr; ++f) {
        val sizes = val::array();
        for (size_t i = 0; SlideReader::fontSize(f, i) != 0; ++i) {
            const uint8_t px = SlideReader::fontSize(f, i);
            sizes.call<void>("push", px);
            bool known = false;
            for (uint8_t p : seen) {
                known = known || p == px;
            }
            if (!known) {
                seen.push_back(px);
                allSizes.call<void>("push", px);
            }
        }
        val named = val::object();
        named.set("required", list({text("font")}));
        named.set("properties", with("font", with("const", text(SlideReader::fontName(f)))));
        const val then = with("properties", with("size", with("enum", sizes)));
        val check = val::object();
        check.set("if", f == SlideReader::standardFont()
                            ? with("not", with("required", list({text("font")})))
                            : named);
        check.set("then", then);
        kindChecks.call<void>("push", check);
        if (f == SlideReader::standardFont()) {
            val also = val::object();
            also.set("if", named);
            also.set("then", then);
            kindChecks.call<void>("push", also);
        }
    }
    val widgets = typed("array");
    widgets.set("items", ref("widget"));
    val widget = typed("object");
    widget.set("minProperties", 1);
    widget.set("maxProperties", 1);
    widget.set("additionalProperties", false);
    widget.set("properties", kindRefs);
    val animationProperties = val::object();
    properties(animationProperties, animationKeys.data(), animationKeys.size(), host);
    val animationSchema = typed("object");
    animationSchema.set("additionalProperties", false);
    animationSchema.set("required", list({text("property"), text("ms")}));
    animationSchema.set("properties", animationProperties);
    defs.set("widgets", widgets);
    defs.set("widget", widget);
    defs.set("font_sizes", with("allOf", kindChecks));
    defs.set("color", with("enum", names(SlideReader::colorName)));
    defs.set("font", with("enum", names(SlideReader::fontName)));
    defs.set("size", with("enum", allSizes));
    defs.set("animation", animationSchema);
    val schema = typed("object");
    schema.set("$schema", text("https://json-schema.org/draft/2020-12/schema"));
    schema.set("additionalProperties", false);
    // A page holds its widgets under page, a template its one widget under template.
    const char* root = templated ? "template" : "page";
    schema.set("required", list({text(root)}));
    schema.set("properties", with(root, ref(templated ? "widget" : "widgets")));
    schema.set("$defs", defs);
    return schema;
}

// Sets the slide of a game outside the firmware that the scene game-slide shows, by the game's id
// and the slide's name such as "comet-run/jackpot", and the values its labels show in braces, an
// object of numbers and texts by their names. The slide is the one the loader read last from the
// game's folder.
void layoutSlide(std::string name, val values) {
    const val keys = val::global("Object").call<val>("keys", values);
    const size_t count = keys["length"].as<size_t>();
    std::vector<std::string> names(count);
    std::vector<std::string> texts(count);
    std::vector<GalleryValue> given(count);
    for (size_t i = 0; i < count; ++i) {
        names[i] = keys[i].as<std::string>();
        const val v = values[names[i]];
        given[i].name = names[i].c_str();
        if (v.isNumber()) {
            given[i].number = static_cast<int32_t>(v.as<double>());
            given[i].text = nullptr;
        } else {
            texts[i] = v.as<std::string>();
            given[i].text = texts[i].c_str();
            given[i].number = 0;
        }
    }
    gallerySlide(name.c_str(), given.data(), count);
}

}   // namespace

EMSCRIPTEN_BINDINGS(layouts) {
    emscripten::function("layoutSlide", &layoutSlide);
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
