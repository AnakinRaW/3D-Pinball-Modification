#include "host-layouts.h"
#include "components/slide-reader.h"
#include "components/yaml-tree.h"
#include "host/views/view-layouts.h"
#include "logging/debug-log.h"
#include <Arduino.h>
#include <stdio.h>
#include <string.h>

namespace {
constexpr size_t FILE_NAME_BYTES = 48;   // a decision: a layout's name with ".yml"

// The widgets, the texts and the tree lie in the PSRAM. The layouts and the tree stay in RAM1,
// since their constructors have to run at the start.
EXTMEM SlideWidget widgets[VIEW_LAYOUT_COUNT][HostLayouts::WIDGETS];
EXTMEM char texts[VIEW_LAYOUT_COUNT][HostLayouts::TEXT_BYTES];
EXTMEM YamlTree::Entry entries[HostLayouts::TREE_ENTRIES];
EXTMEM char treeText[HostLayouts::TREE_TEXT_BYTES];
YamlTree tree(entries, HostLayouts::TREE_ENTRIES, treeText, HostLayouts::TREE_TEXT_BYTES);
SlideLayout layouts[VIEW_LAYOUT_COUNT];
bool begun = false;

/// Hands what the tree finds to a file report under the file's name.
class TreeReport : public YamlTree::Report {
public:
    TreeReport(const char* file, FileReport& report) : file(file), report(report) {}

    void found(const YamlTree::Problem& p) override {
        report.found({file, uint16_t(p.line), uint16_t(p.column), p.text});
    }

private:
    const char* file;
    FileReport& report;
};

/// Drops every problem, which the slide reader writes to the debug output as well.
class Silent : public FileReport {
public:
    void found(const FileProblem&) override {}
};

/// Gets the place of a layout by its name, VIEW_LAYOUT_COUNT where there is none.
size_t placeOf(const char* name) {
    for (size_t i = 0; i < VIEW_LAYOUT_COUNT; ++i) {
        if (strcmp(VIEW_LAYOUT_FILES[i].name, name) == 0) {
            return i;
        }
    }
    return VIEW_LAYOUT_COUNT;
}

/// Reads a text into the layout at @p i.
bool read(size_t i, const char* yaml, size_t bytes, FileReport& report) {
    char file[FILE_NAME_BYTES];
    snprintf(file, sizeof file, "%s.yml", VIEW_LAYOUT_FILES[i].name);
    layouts[i].assign(widgets[i], HostLayouts::WIDGETS, texts[i], HostLayouts::TEXT_BYTES);
    TreeReport treeReport(file, report);
    if (!tree.parse(yaml, bytes, treeReport)) {
        DEBUG_LOG("HostLayouts: %s does not parse\n", file);
        return false;
    }
    const bool ok = SlideReader::read(tree, file, SlideReader::Format::HOST, layouts[i], report);
    tree.clear();
    return ok;
}
}   // namespace

bool HostLayouts::begin(FileReport& report) {
    if (begun) {
        return true;
    }
    begun = true;
    bool ok = true;
    for (size_t i = 0; i < VIEW_LAYOUT_COUNT; ++i) {
        ok = read(i, VIEW_LAYOUT_FILES[i].text, VIEW_LAYOUT_FILES[i].bytes, report) && ok;
    }
    return ok;
}

SlideLayout* HostLayouts::find(const char* name) {
    if (!begun) {
        Silent silent;
        begin(silent);
    }
    const size_t i = placeOf(name);
    if (i == VIEW_LAYOUT_COUNT) {
        DEBUG_LOG("HostLayouts::find: no layout is called %s\n", name);
        return nullptr;
    }
    return &layouts[i];
}

bool HostLayouts::replace(const char* name, const char* yaml, size_t bytes, FileReport& report) {
    const size_t i = placeOf(name);
    if (i == VIEW_LAYOUT_COUNT) {
        DEBUG_LOG("HostLayouts::replace: no layout is called %s\n", name);
        return false;
    }
    if (!begun) {
        Silent silent;
        begin(silent);
    }
    return read(i, yaml, bytes, report);
}

size_t HostLayouts::count() {
    return VIEW_LAYOUT_COUNT;
}

const char* HostLayouts::name(size_t i) {
    return i < VIEW_LAYOUT_COUNT ? VIEW_LAYOUT_FILES[i].name : nullptr;
}

const char* HostLayouts::text(size_t i, size_t& bytes) {
    bytes = i < VIEW_LAYOUT_COUNT ? VIEW_LAYOUT_FILES[i].bytes : 0;
    return i < VIEW_LAYOUT_COUNT ? VIEW_LAYOUT_FILES[i].text : nullptr;
}
