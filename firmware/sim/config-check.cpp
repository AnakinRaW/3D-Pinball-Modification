// Checks a machine config for the Arcade as the firmware's config component reads it at the start:
// the same YAML tree, the same room for entries, and the same largest file. The Arcade
// shows the problems before it writes the file onto the card.
#include "components/config.h"
#include "components/yaml-tree.h"
#include <emscripten/bind.h>
#include <string>

namespace {

/// Collects every problem the tree finds as an object for JavaScript.
class ProblemList final : public YamlTree::Report {
public:
    void found(const YamlTree::Problem& p) override {
        emscripten::val problem = emscripten::val::object();
        problem.set("line", p.line);
        problem.set("column", p.column);
        problem.set("text", std::string(p.text));
        problem.set("broken", Config::rejects(p));
        list.call<void>("push", problem);
    }

    emscripten::val list = emscripten::val::array();
};

YamlTree::Entry entries[Config::ENTRIES];
// the names and the values never take more than the file they come from
char text[Config::FILE_BYTES];

/// Gets every problem the config component's parser would find in a file, each with its line, its
/// column, its text and whether it leaves every setting at its default. The Arcade checks the
/// schema in TypeScript.
emscripten::val checkConfig(const std::string& yaml) {
    ProblemList problems;
    if (yaml.size() > Config::FILE_BYTES) {
        const std::string larger = "larger than " + std::to_string(Config::FILE_BYTES) +
                                   " bytes, every setting at its default";
        problems.found({1, 1, larger.c_str(), true, false});
        return problems.list;
    }
    YamlTree tree(entries, Config::ENTRIES, text, sizeof text);
    tree.parse(yaml.data(), yaml.size(), problems, YamlTree::Names::WORDS);
    return problems.list;
}

}   // namespace

EMSCRIPTEN_BINDINGS(config_check) {
    emscripten::function("checkConfig", &checkConfig);
}
