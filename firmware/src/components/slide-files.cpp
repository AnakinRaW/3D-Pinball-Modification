#include "slide-files.h"
#include "core/clock.h"
#include "logging/debug-log.h"
#include "logging/logger.h"
#include <Arduino.h>
#include <stdio.h>
#include <string.h>

namespace {
constexpr size_t FILE_NAME_BYTES = 48;   // a decision: a layout's path on the card
constexpr char WHO[] = "layouts";        // the writer's name in the log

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
}   // namespace

SlideFiles::SlideFiles(const SlideFile* files, size_t count, const Rooms& rooms,
                       ContractOf contractOf)
    : files(files), fileCount(count), rooms(rooms), contractOf(contractOf),
      tree(rooms.entries, TREE_ENTRIES, rooms.treeText, TREE_TEXT_BYTES) {
    for (size_t i = 0; i < fileCount; ++i) {
        rooms.starts[i] = 0;
    }
}

/// Gets the place of a layout by its name, the count of files where there is none.
size_t SlideFiles::placeOf(const char* name) const {
    for (size_t i = 0; i < fileCount; ++i) {
        if (strcmp(files[i].name, name) == 0) {
            return i;
        }
    }
    return fileCount;
}

/// Moves the widgets of every layout but the one at @p skip together at the start of the room, in
/// the order they lie in, and gets the first widget past them.
uint16_t SlideFiles::pack(size_t skip) {
    SlideLayout* layouts = rooms.layouts;
    uint16_t* starts = rooms.starts;
    uint16_t end = 0;
    uint16_t floor = 0;   // the first start not moved yet
    bool any = true;
    while (any) {
        any = false;
        size_t next = fileCount;
        for (size_t i = 0; i < fileCount; ++i) {
            if (i != skip && layouts[i].size() != 0 && starts[i] >= floor &&
                (next == fileCount || starts[i] < starts[next])) {
                next = i;
            }
        }
        if (next != fileCount) {
            any = true;
            floor = uint16_t(starts[next] + 1);
            // The runs below this one have moved down already, so its new start lies at or below
            // its old.
            layouts[next].moveWidgets(&rooms.widgets[end]);
            starts[next] = end;
            end = uint16_t(end + layouts[next].size());
        }
    }
    return end;
}

/// Reads a text into the layout at @p i, with @p file the name its problems carry.
///
/// The layout's earlier widgets give their room back, and the new ones take the room's free end.
bool SlideFiles::read(size_t i, const char* file, const char* yaml, size_t bytes,
                      FileReport& report) {
    SlideLayout& layout = rooms.layouts[i];
    const uint16_t start = pack(i);
    const uint16_t free = uint16_t(ALL_WIDGETS - start);
    rooms.starts[i] = start;
    layout.assign(&rooms.widgets[start], free < WIDGETS ? free : WIDGETS, rooms.texts[i],
                  TEXT_BYTES, rooms.moves[i], TRANSITIONS);
    TreeReport treeReport(file, report);
    bool ok = tree.parse(yaml, bytes, treeReport);
    if (ok) {
        const SlideReader::Format format =
            files[i].slide ? SlideReader::Format::SLIDE : SlideReader::Format::HOST;
        ok = SlideReader::read(tree, file, format, layout, report, contractOf(files[i].name));
        tree.clear();
    } else {
        DEBUG_LOG("SlideFiles: %s does not parse\n", file);
    }
    // The layout ends its run at the widgets it holds, so the next read takes the rest.
    layout.moveWidgets(&rooms.widgets[start]);
    return ok;
}

/// Reads the file the firmware carries into the layout at @p i.
bool SlideFiles::readCarried(size_t i, FileReport& report) {
    char file[FILE_NAME_BYTES];
    snprintf(file, sizeof file, "%s.yml", files[i].name);
    return read(i, file, files[i].text, files[i].bytes, report);
}

/// Reads the layout at @p i from its file on the card, where the card holds one.
///
/// A file that is missing or rejected leaves the layout without a read file.
///
/// @param bytes  Gets the size of the file read, 0 where the card held none.
SlideFiles::CardLayout SlideFiles::readCard(size_t i, const FileSystem& card, FileReport& report,
                                            CardWait* wait, size_t& bytes) {
    bytes = 0;
    const char* path = files[i].path;
    FileRequest r;
    card.openFull(path).read(0, rooms.cardText, CARD_FILE_BYTES, r);
    while (wait != nullptr && r.status() == FileStatus::PENDING) {
        wait->waiting();
    }
    // A card that does not read is reported by the storage, so the layout takes the firmware's
    // file without a further line.
    if (!r.wait()) {
        DEBUG_LOG("SlideFiles: %s unreadable\n", path);
        return CardLayout::MISSING;
    }
    if (r.fileSize() > CARD_FILE_BYTES) {
        logWarning(WHO, "%s larger than %u bytes, the firmware's layout stands", path,
                   unsigned(CARD_FILE_BYTES));
        return CardLayout::REJECTED;
    }
    if (r.bytes() == 0) {
        return CardLayout::MISSING;
    }
    Counted counted(report);
    if (!read(i, path, rooms.cardText, r.bytes(), counted) || counted.problems != 0) {
        logWarning(WHO, "%s holds a mistake, the firmware's layout stands", path);
        return CardLayout::REJECTED;
    }
    logInfo(WHO, "%s takes the place of the firmware's layout", path);
    bytes = r.bytes();
    return CardLayout::READ;
}

/// Reads every layout the firmware carries, once, where begin() has not read them.
void SlideFiles::loadCarried() {
    if (loaded) {
        return;
    }
    loaded = true;
    Silent silent;
    for (size_t i = 0; i < fileCount; ++i) {
        readCarried(i, silent);
    }
}

bool SlideFiles::begin(const FileSystem& card, FileReport& report, CardWait* wait) {
    loaded = true;
    bool ok = true;
    // NOLINTNEXTLINE(clang-analyzer-deadcode.DeadStores): only the debug build's log line reads it
    const uint32_t startedUs = nowUs();
    size_t total = 0;      // the bytes of every file read
    size_t held = 0;       // the widgets of every layout
    uint32_t cardUs = 0;   // the time the card's files took, read or missing
    for (size_t i = 0; i < fileCount; ++i) {
        size_t bytes = 0;
        const uint32_t askedUs = nowUs();
        const CardLayout found = readCard(i, card, report, wait, bytes);
        cardUs += nowUs() - askedUs;
        if (found == CardLayout::REJECTED) {
            ok = false;
        }
        if (found != CardLayout::READ) {
            ok = readCarried(i, report) && ok;
            bytes = files[i].bytes;
        }
        total += bytes;
        held += rooms.layouts[i].size();
    }
    DEBUG_LOG("SlideFiles: %u layouts of %u bytes and %u of %u widgets read in %lu us, %lu us of "
              "them on the card\n",
              unsigned(fileCount), unsigned(total), unsigned(held), unsigned(ALL_WIDGETS),
              static_cast<unsigned long>(nowUs() - startedUs), static_cast<unsigned long>(cardUs));
    return ok;
}

const SlideLayout* SlideFiles::find(const char* name) {
    loadCarried();
    const size_t i = placeOf(name);
    if (i == fileCount) {
        DEBUG_LOG("SlideFiles::find: no layout is called %s\n", name);
        return nullptr;
    }
    return &rooms.layouts[i];
}

bool SlideFiles::replace(const char* name, const char* yaml, size_t bytes, FileReport& report) {
    const size_t i = placeOf(name);
    if (i == fileCount) {
        DEBUG_LOG("SlideFiles::replace: no layout is called %s\n", name);
        return false;
    }
    loadCarried();
    char file[FILE_NAME_BYTES];
    snprintf(file, sizeof file, "%s.yml", name);
    const bool ok = read(i, file, yaml, bytes, report);
    // A view fills its widgets without a check, so a text that lacks one leaves the carried file.
    const SlideReader::Contract* contract = contractOf(name);
    if (contract != nullptr && !SlideReader::meets(rooms.layouts[i], *contract)) {
        Silent silent;
        readCarried(i, silent);
    }
    return ok;
}

const char* SlideFiles::name(size_t i) const {
    return i < fileCount ? files[i].name : nullptr;
}

const char* SlideFiles::text(size_t i, size_t& bytes) const {
    bytes = i < fileCount ? files[i].bytes : 0;
    return i < fileCount ? files[i].text : nullptr;
}
