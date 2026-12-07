#include "host-layouts.h"
#include "components/slide-reader.h"
#include "components/yaml-tree.h"
#include "core/clock.h"
#include "host/file-system-access.h"
#include "host/views/view-contracts.h"
#include "host/views/view-layouts.h"
#include "logging/debug-log.h"
#include "logging/logger.h"
#include <Arduino.h>
#include <stdio.h>
#include <string.h>

namespace {
constexpr size_t FILE_NAME_BYTES = 48;   // a decision: a layout's path on the card
constexpr char WHO[] = "layouts";        // the writer's name in the log

// The widgets, the texts, the transitions and the tree lie in the PSRAM. The layouts and the tree
// stay in RAM1, since their constructors have to run at the start. The layouts take their widgets
// from one room, each a run of it, where the rooms for text and transitions are one to a layout.
EXTMEM SlideWidget widgets[HostLayouts::ALL_WIDGETS];
EXTMEM char texts[VIEW_LAYOUT_COUNT][HostLayouts::TEXT_BYTES];
EXTMEM SlideTransition moves[VIEW_LAYOUT_COUNT][HostLayouts::TRANSITIONS];
EXTMEM YamlTree::Entry entries[HostLayouts::TREE_ENTRIES];
EXTMEM char treeText[HostLayouts::TREE_TEXT_BYTES];
EXTMEM char cardText[HostLayouts::CARD_FILE_BYTES];
YamlTree tree(entries, HostLayouts::TREE_ENTRIES, treeText, HostLayouts::TREE_TEXT_BYTES);
SlideLayout layouts[VIEW_LAYOUT_COUNT];
uint16_t starts[VIEW_LAYOUT_COUNT] = {};   // each layout's first widget in widgets
bool loaded = false;                       // the layouts hold a read file each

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

/// Hands every problem on to a report and counts them.
class Counted : public FileReport {
public:
    explicit Counted(FileReport& report) : report(report) {}

    void found(const FileProblem& p) override {
        ++problems;
        report.found(p);
    }

    uint32_t problems = 0;

private:
    FileReport& report;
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

/// Moves the widgets of every layout but the one at @p skip together at the start of the room, in
/// the order they lie in, and gets the first widget past them.
uint16_t pack(size_t skip) {
    bool moved[VIEW_LAYOUT_COUNT] = {};
    uint16_t end = 0;
    for (;;) {
        size_t next = VIEW_LAYOUT_COUNT;
        for (size_t i = 0; i < VIEW_LAYOUT_COUNT; ++i) {
            if (i != skip && !moved[i] && layouts[i].size() != 0 &&
                (next == VIEW_LAYOUT_COUNT || starts[i] < starts[next])) {
                next = i;
            }
        }
        if (next == VIEW_LAYOUT_COUNT) {
            return end;
        }
        // The runs below this one have moved down already, so its new start lies at or below
        // its old.
        moved[next] = true;
        layouts[next].moveWidgets(&widgets[end]);
        starts[next] = end;
        end = uint16_t(end + layouts[next].size());
    }
}

/// Reads a text into the layout at @p i, with @p file the name its problems carry.
///
/// The layout's earlier widgets give their room back, and the new ones take the room's free end.
bool read(size_t i, const char* file, const char* yaml, size_t bytes, FileReport& report) {
    const uint16_t start = pack(i);
    const uint16_t free = uint16_t(HostLayouts::ALL_WIDGETS - start);
    starts[i] = start;
    layouts[i].assign(&widgets[start], free < HostLayouts::WIDGETS ? free : HostLayouts::WIDGETS,
                      texts[i], HostLayouts::TEXT_BYTES, moves[i], HostLayouts::TRANSITIONS);
    TreeReport treeReport(file, report);
    bool ok = tree.parse(yaml, bytes, treeReport);
    if (ok) {
        const SlideReader::Format format =
            VIEW_LAYOUT_FILES[i].slide ? SlideReader::Format::SLIDE : SlideReader::Format::HOST;
        ok = SlideReader::read(tree, file, format, layouts[i], report,
                               viewContract(VIEW_LAYOUT_FILES[i].name));
        tree.clear();
    } else {
        DEBUG_LOG("HostLayouts: %s does not parse\n", file);
    }
    // The layout ends its run at the widgets it holds, so the next read takes the rest.
    layouts[i].moveWidgets(&widgets[start]);
    return ok;
}

/// Reads the file the firmware carries into the layout at @p i.
bool readCarried(size_t i, FileReport& report) {
    char file[FILE_NAME_BYTES];
    snprintf(file, sizeof file, "%s.yml", VIEW_LAYOUT_FILES[i].name);
    return read(i, file, VIEW_LAYOUT_FILES[i].text, VIEW_LAYOUT_FILES[i].bytes, report);
}

/// What the card held for a layout.
enum class CardLayout : uint8_t { MISSING, READ, REJECTED };

/// Reads the layout at @p i from its file on the card, where the card holds one.
///
/// A file that is missing or rejected leaves the layout without a read file.
///
/// @param bytes  Gets the size of the file read, 0 where the card held none.
CardLayout readCard(size_t i, const FileSystem& files, FileReport& report, size_t& bytes) {
    bytes = 0;
    const char* path = VIEW_LAYOUT_FILES[i].path;
    FileRequest r;
    FileSystemAccess::openFull(files, path).read(0, cardText, sizeof cardText, r);
    // A card that does not read is reported by the storage, so the layout takes the firmware's
    // file without a further line.
    if (!r.wait()) {
        DEBUG_LOG("HostLayouts: %s unreadable\n", path);
        return CardLayout::MISSING;
    }
    if (r.fileSize() > sizeof cardText) {
        logWarning(WHO, "%s larger than %u bytes, the firmware's layout stands", path,
                   unsigned(sizeof cardText));
        return CardLayout::REJECTED;
    }
    if (r.bytes() == 0) {
        return CardLayout::MISSING;
    }
    Counted counted(report);
    if (!read(i, path, cardText, r.bytes(), counted) || counted.problems != 0) {
        logWarning(WHO, "%s holds a mistake, the firmware's layout stands", path);
        return CardLayout::REJECTED;
    }
    logInfo(WHO, "%s takes the place of the firmware's layout", path);
    bytes = r.bytes();
    return CardLayout::READ;
}

/// Reads every layout the firmware carries, once, where begin() has not read them.
void loadCarried() {
    if (loaded) {
        return;
    }
    loaded = true;
    Silent silent;
    for (size_t i = 0; i < VIEW_LAYOUT_COUNT; ++i) {
        readCarried(i, silent);
    }
}
}   // namespace

bool HostLayouts::begin(const FileSystem& files, FileReport& report) {
    loaded = true;
    bool ok = true;
    // NOLINTNEXTLINE(clang-analyzer-deadcode.DeadStores): only the debug build's log line reads it
    const uint32_t startedUs = nowUs();
    size_t total = 0;      // the bytes of every file read
    size_t held = 0;       // the widgets of every layout
    uint32_t cardUs = 0;   // the time the card's files took, read or missing
    for (size_t i = 0; i < VIEW_LAYOUT_COUNT; ++i) {
        size_t bytes = 0;
        const uint32_t askedUs = nowUs();
        const CardLayout card = readCard(i, files, report, bytes);
        cardUs += nowUs() - askedUs;
        if (card == CardLayout::REJECTED) {
            ok = false;
        }
        if (card != CardLayout::READ) {
            ok = readCarried(i, report) && ok;
            bytes = VIEW_LAYOUT_FILES[i].bytes;
        }
        total += bytes;
        held += layouts[i].size();
    }
    DEBUG_LOG("HostLayouts: %u layouts of %u bytes and %u of %u widgets read in %lu us, %lu us of "
              "them on the card\n",
              unsigned(VIEW_LAYOUT_COUNT), unsigned(total), unsigned(held),
              unsigned(HostLayouts::ALL_WIDGETS), static_cast<unsigned long>(nowUs() - startedUs),
              static_cast<unsigned long>(cardUs));
    return ok;
}

const SlideLayout* HostLayouts::find(const char* name) {
    loadCarried();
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
    loadCarried();
    char file[FILE_NAME_BYTES];
    snprintf(file, sizeof file, "%s.yml", name);
    const bool ok = read(i, file, yaml, bytes, report);
    // A view fills its widgets without a check, so a text that lacks one leaves the carried file.
    const SlideReader::Contract* contract = viewContract(name);
    if (contract != nullptr && !SlideReader::meets(layouts[i], *contract)) {
        Silent silent;
        readCarried(i, silent);
    }
    return ok;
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
